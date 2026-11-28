/*
** bundle.c  Saffron VLIW instruction bundler
**
** Strategy: run saffron_plan_bundles() once per section at the start of
** each resolve pass.  It rebuilds the bundle table from scratch every pass.
** instruction_size() returns 0 for members and BUNDLE_SIZE for heads, so
** vasm's multi-pass resolver naturally recomputes label PCs and branch
** offsets with the new, smaller code layout.
**
** Restrictions (conservative first implementation):
**  - Only ALU / memory instructions are packed (no control / system ops).
**  - Instructions with unresolved immediates or branch targets are skipped.
**  - Bundle group boundaries: any LABEL atom forces a new bundle.
**  - Hazard check: RAW (read-after-write) and WAW (write-after-write) on
**    integer registers prevent two instructions from sharing a bundle.
**    WAR (write-after-read) is safe in VLIW simultaneous execution.
*/

#include <stdlib.h>
#include <string.h>

#include "vasm.h"
/* cpu.h is included transitively via vasm.h */
#include "bundle.h"

/* -------------------------------------------------------------------------
 * Global bundle table (rebuilt each resolve pass)
 * ------------------------------------------------------------------------- */

static bundle_entry *bundle_list  = NULL;
static instruction **member_arr   = NULL;   /* flat array of member inst ptrs */
static int           member_count = 0;
static int           member_cap   = 0;

static void free_bundle_table(void)
{
    bundle_entry *e = bundle_list, *next;
    while (e) {
        next = e->next;
        myfree(e);
        e = next;
    }
    bundle_list  = NULL;
    member_count = 0;
    /* keep member_arr allocation; it grows monotonically */
}

static void add_member(instruction *ip)
{
    if (member_count >= member_cap) {
        member_cap = member_cap ? member_cap * 2 : 64;
        member_arr = myrealloc(member_arr,
                               (size_t)member_cap * sizeof(*member_arr));
    }
    member_arr[member_count++] = ip;
}

static bundle_entry *new_bundle_entry(instruction *head, int pred_reg)
{
    bundle_entry *e = mymalloc(sizeof(*e));
    e->head      = head;
    e->n_members = 0;
    e->pred_reg  = pred_reg;
    memset(e->members, 0, sizeof(e->members));
    e->next      = bundle_list;
    bundle_list  = e;
    return e;
}

/* -------------------------------------------------------------------------
 * Register analysis helpers
 * ------------------------------------------------------------------------- */

static void get_writes(instruction *ip, int *out, int *n)
{
    *n = 0;
    mnemonic *mn = &mnemonics[ip->code];
    if (mn->ext.flags & (MF_CTRL | MF_SYS)) return;

    /* op[0] is the destination register for most instructions */
    operand *op0 = ip->op[0];
    if (op0 && op0->type == OP_REG && op0->reg > 0) /* skip r0 = zero */
        out[(*n)++] = op0->reg;
}

static void get_reads(instruction *ip, int *out, int *n)
{
    *n = 0;
    mnemonic *mn = &mnemonics[ip->code];
    if (mn->ext.flags & (MF_CTRL | MF_SYS)) return;

    operand *op0 = ip->op[0];
    operand *op1 = ip->op[1];
    operand *op2 = ip->op[2];

    /* op[0] is a memory base address read in ST/LDS/LD variants */
    if (op0 && (op0->type == OP_MEM || op0->type == OP_MEM_OFF ||
                op0->type == OP_MEM_REG) && op0->reg > 0)
        out[(*n)++] = op0->reg;

    /* op[1] is rs1 */
    if (op1 && op1->type == OP_REG && op1->reg > 0)
        out[(*n)++] = op1->reg;
    else if (op1 && (op1->type == OP_MEM || op1->type == OP_MEM_OFF) &&
             op1->reg > 0)
        out[(*n)++] = op1->reg;

    /* op[2] is rs2 when it's a register operand */
    if (op2 && op2->type == OP_REG && op2->reg > 0)
        out[(*n)++] = op2->reg;
}

/* Returns 1 if packing instructions A and B into the same bundle would
   cause a RAW or WAW hazard on any integer register. */
static int has_hazard(instruction *a, instruction *b)
{
    int wa[4], ra[8], wb[4], rb[8];
    int nwa, nra, nwb, nrb;

    get_writes(a, wa, &nwa);
    get_reads(a,  ra, &nra);
    get_writes(b, wb, &nwb);
    get_reads(b,  rb, &nrb);

    /* RAW: a writes register that b reads */
    for (int i = 0; i < nwa; i++)
        for (int j = 0; j < nrb; j++)
            if (wa[i] == rb[j]) return 1;

    /* WAW: both write the same register */
    for (int i = 0; i < nwa; i++)
        for (int j = 0; j < nwb; j++)
            if (wa[i] == wb[j]) return 1;

    /* WAR (a reads, b writes) is safe in VLIW simultaneous execution */
    return 0;
}

/* -------------------------------------------------------------------------
 * Bundleability filter
 * Returns 1 if this instruction may be packed with others.
 * Conservatively excludes control/system ops and anything with unresolved
 * or PC-relative operands (those have relocations that we'd need to fix).
 * ------------------------------------------------------------------------- */
static int is_bundleable(instruction *ip, section *sec, taddr pc)
{
    mnemonic *mn = &mnemonics[ip->code];

    /* Control and system instructions stay solo (slot 0 is unique). */
    /* MF_STACK instructions required specific ordering that is not being maintained currently, dont bundle for now */
    if (mn->ext.flags & (MF_CTRL | MF_SYS | MF_BRANCH | MF_STACK) || mn->ext.opcode == 0x50 || mn->ext.opcode == 0x51)
        return 0;

    /* Skip instructions with any unresolved or external operands
       (they would produce relocations that need offset adjustment). */
    for (int i = 0; i < MAX_OPERANDS; i++) {
        operand *op = ip->op[i];
        if (!op) continue;

        if (op->type == OP_REL || op->type == OP_ABS)
            return 0;   /* branch / jump target */

        if (op->value) {
            taddr val;
            if (!eval_expr(op->value, &val, sec, pc))
                return 0;   /* forward reference — not yet resolved */
        }
    }
    return 1;
}

/* -------------------------------------------------------------------------
 * saffron_plan_bundles
 *
 * Walk the section's atom list once, assign consecutive bundleable
 * INSTRUCTION atoms to bundle groups.  The first atom in a group becomes
 * the head (size = BUNDLE_SIZE); the rest become members (size = 0).
 *
 * A LABEL atom forces a bundle boundary: the instruction immediately after
 * a label must be a new bundle head (so branch targets always land at a
 * bundle start).
 * ------------------------------------------------------------------------- */
void saffron_plan_bundles(section *sec)
{
    free_bundle_table();

    bundle_entry *cur         = NULL;   /* current open bundle */
    int           after_label = 1;     /* start of section = new bundle boundary */
    int           pending_pred = 0;    /* pred reg set by a preceding "pred rN" insn */
    taddr         pc = sec->org;

    for (atom *a = sec->first; a; a = a->next) {
        /* Keep a rough PC estimate for eval_expr calls in is_bundleable. */
        pc += (taddr)a->lastsize;   /* approximation; exact value not critical */

        if (a->type == LABEL) {
            after_label = 1;   /* force new bundle after this label */
            cur = NULL;
            continue;
        }

        if (a->type != INSTRUCTION) {
            /* Any non-instruction atom (DATA, SPACE, OPTS, …) breaks the run. */
            cur = NULL;
            after_label = 1;
            continue;
        }

        instruction *ip = a->content.inst;
        if (ip->code < 0)
            continue;   /* invalid / placeholder */

        /* PRED pseudo-instruction: note the predicate register and keep going.
         * Does not break the current bundle group or force a new boundary. */
        if (mnemonics[ip->code].ext.flags & MF_PRED) {
            pending_pred = (ip->op[0] && ip->op[0]->type == OP_REG)
                           ? ip->op[0]->reg : 0;
            continue;
        }

        if (!is_bundleable(ip, sec, pc)) {
            /* Non-bundleable instruction: must be its own bundle. */
            pending_pred = 0;  /* pred annotation consumed (or lost) */
            cur = NULL;
            after_label = 1;
            continue;
        }

        if (after_label || cur == NULL || cur->n_members >= 2) {
            /* Start a new bundle: this instruction is the head (slot 1). */
            cur = new_bundle_entry(ip, pending_pred);
            pending_pred = 0;
            after_label = 0;
        } else {
            /* Try to add to the current bundle — check hazards with all
               instructions already assigned (head + existing members).
               Execution order within the bundle: slot1 → slot2 → slot3 → slot0(ignored).
               head occupies slot 1 (runs first); members[m] occupy slots 1..3. */
            int conflict = 0;

            /* Head (slot 0, runs last) vs new instruction (will be a member,
               runs before head):
               - head writes R, new reads R → TRUE hazard (new runs first, sees old R)
               - new writes R, head reads R → safe (head runs after, sees new R)
               - WAW → hazard
               has_hazard(head, new) catches both RAW(head→new) and WAW correctly. */
            //if (has_hazard(cur->head, ip))
                //conflict = 1;

            /* Existing member[m] (slot m+1) vs new instruction (slot n_members+1).
               Member[m] runs before the new instruction in execution order.
               - member writes R, new reads R → forward dep (safe via dep bits, allow)
               - new writes R, member reads R → WAR in execution order (safe, allow)
               - WAW → hazard (both write same reg)
               Only block WAW here; forward RAW is handled by dep bits. */
            for (int m = 0; m < cur->n_members && !conflict; m++) {
                int wa[4], wb[4]; int nwa = 0, nwb = 0;
                get_writes(cur->members[m], wa, &nwa);
                get_writes(ip, wb, &nwb);
                for (int i = 0; i < nwa && !conflict; i++)
                    for (int j = 0; j < nwb && !conflict; j++)
                        if (wa[i] == wb[j]) conflict = 1;  /* WAW */
            }

            if (conflict) {
                /* Start a fresh bundle with this instruction as head. */
                cur = new_bundle_entry(ip, 0);  /* pred only applies to first head in group */
            } else {
                /* Pack into current bundle as a member. */
                cur->members[cur->n_members++] = ip;
                add_member(ip);
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * Public lookup functions
 * ------------------------------------------------------------------------- */

bundle_entry *saffron_find_bundle(instruction *ip)
{
    for (bundle_entry *e = bundle_list; e; e = e->next)
        if (e->head == ip && e->n_members > 0)
            return e;
    return NULL;
}

int saffron_is_member(instruction *ip)
{
    for (int i = 0; i < member_count; i++)
        if (member_arr[i] == ip) return 1;
    return 0;
}

/* -------------------------------------------------------------------------
 * saffron_encode_bundle
 *
 * Called by eval_instruction() when 'ip' is a bundle head with members.
 * We call the raw (bundle-unaware) encoder for each instruction, extract
 * its slot 0 bytes (where eval_instruction_raw places solo ALU ops), and
 * assemble one merged 32-byte bundle.
 *
 * Slot layout:
 *   slot 0 = control instruction      (ignored)
 *   slot 1 = head instruction         (executes first)
 *   slot 2 = members[0]
 *   slot 3 = members[1]               (executes LAST in hardware: after slots 1&2)
 *
 * Dependency bits (dep_raw in header bits [31:16]) are computed for forward
 * RAW dependencies among the member slots (1→2, 1→3, 2→3) so the emulator
 * can apply result forwarding via its apply_fwd mechanism.
 * ------------------------------------------------------------------------- */

/* Forward declaration — implemented in cpu.c */
extern dblock *eval_instruction_raw(instruction *ip, section *sec, taddr pc);

/* NOP slot value: opcode 0x60 in bits [55:48] */
static void write_nop_slot(unsigned char *buf)
{
    uint64_t v = ((uint64_t)0x60) << 48;
    for (int i = 0; i < 7; i++) {
        buf[i] = (unsigned char)(v & 0xFF);
        v >>= 8;
    }
}

/* dep_raw bit index for dep[s][m] (slot s depends on slot m).
   Matches the dep_order[] table in cpu.cc fetch_and_decode.
   -1 = self-dependency (invalid). */
static const int8_t dep_bit[4][4] = {
    /* dep[0][*] */ { -1,  4,  5,  6 },
    /* dep[1][*] */ {  7, -1,  8,  9 },
    /* dep[2][*] */ { 10, 11, -1, 12 },
    /* dep[3][*] */ { 13, 14, 15, -1 },
};

dblock *saffron_encode_bundle(bundle_entry *be, section *sec, taddr pc)
{
    dblock *result = new_dblock();
    result->size = BUNDLE_SIZE;
    result->data = mymalloc(BUNDLE_SIZE);
    memset(result->data, 0, BUNDLE_SIZE);

    /* Fill all slots with NOP */
    write_nop_slot(result->data +  0);   /* slot 0 */
    write_nop_slot(result->data +  7);   /* slot 1 */
    write_nop_slot(result->data + 14);   /* slot 2 */
    write_nop_slot(result->data + 21);   /* slot 3 */

    uint8_t slot_en = 0;

    /* Helper: encode one instruction and place its active slot into result */
    /*   raw_slot_offset = byte offset of the active slot in the raw 32-byte dblock
         dst_slot        = target slot index (0-3) in the merged bundle            */
    instruction *all[4];
    int dst_slots[4];
    int n = 0;

    all[n] = be->head; dst_slots[n++] = 1;   /* head → slot 1 */
    for (int m = 0; m < be->n_members; m++) {
        all[n] = be->members[m];
        dst_slots[n++] = 2 + m;              /* member 0→2, 1→3 */
    }

    for (int i = 0; i < n; i++) {
        /* Call the raw encoder (not bundle-aware) */
        dblock *raw = eval_instruction_raw(all[i], sec, pc);

        /* All ALU instructions land in slot 1 of the raw bundle (bytes 7-13).
           Extract those 7 bytes and place them at the destination slot. */
        int src_off = 7;   /* ALU always at slot 1 in raw encoding */
        int dst_off = dst_slots[i] * 7;

        memcpy(result->data + dst_off, raw->data + src_off, SLOT_BYTES);
        slot_en |= (uint8_t)(1 << dst_slots[i]);

        myfree(raw->data);
        myfree(raw);
    }

    /* Compute dep bits for forward RAW deps among member slots (1, 2, 3).
       Execution order: slot1 → slot2 → slot3 → slot0.
       For each pair (s_slot > m_slot, both in 1..3): if slot m_slot writes
       a register that slot s_slot reads, set dep[s_slot][m_slot].
       dep[0][*] forwarding is not applied by the emulator (apply_fwd(0)
       checks m < 0 only), so we skip slot-0 deps here. */
    uint16_t dep_raw = 0;
    /* all[1..n-1] are the members in slot order 1..n-1 */
    for (int si = 2; si < n; si++) {          /* s_slot = si (2 or 3) */
        for (int mi = 1; mi < si; mi++) {     /* m_slot = mi (1..si-1) */
            int wm[4], rs[8]; int nwm = 0, nrs = 0;
            get_writes(all[mi], wm, &nwm);
            get_reads (all[si], rs, &nrs);
            for (int i = 0; i < nwm; i++)
                for (int j = 0; j < nrs; j++)
                    if (wm[i] == rs[j]) {
                        int bit = dep_bit[si][mi];
                        if (bit >= 0) dep_raw |= (uint16_t)(1u << bit);
                    }
        }
    }

    /* Bundle header: DEP[31:16] | SLOT_EN[15:12] | PRED[11:8] | XFLAGS[7:0] */
    uint32_t hdr = ((uint32_t)dep_raw           << 16)
                 | ((uint32_t)(slot_en  & 0x0F) << 12)
                 | ((uint32_t)(be->pred_reg & 0x0F) << 8);
    result->data[28] = (unsigned char)( hdr        & 0xFF);
    result->data[29] = (unsigned char)((hdr >>  8) & 0xFF);
    result->data[30] = (unsigned char)((hdr >> 16) & 0xFF);
    result->data[31] = (unsigned char)((hdr >> 24) & 0xFF);

    result->relocs = NULL;
    return result;
}
