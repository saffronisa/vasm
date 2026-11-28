/*
** bundle.h  Saffron VLIW instruction bundler
**
** Plans multi-slot bundles from consecutive instruction atoms.
** Called once per section per resolve pass so that vasm's multi-pass
** resolver naturally corrects all branch offsets as bundle members
** collapse to size 0.
*/

#ifndef SAFFRON_BUNDLE_H
#define SAFFRON_BUNDLE_H

/* vasm.h must be included before this header (vasm convention: no re-include). */

/*
 * A bundle_entry records one planned 32-byte bundle.
 * 'head' is the INSTRUCTION atom that keeps size=BUNDLE_SIZE.
 * Each 'member' atom will return size=0 from instruction_size().
 * During assemble(), eval_instruction() on the head calls encode_bundle()
 * which encodes all slots into one 32-byte dblock.
 */
typedef struct bundle_entry {
    struct bundle_entry *next;
    instruction *head;         /* head atom's instruction (stays at 32 bytes) */
    instruction *members[2];   /* up to 2 extra ALU instructions (slots 2&3) */
    int n_members;             /* 0..2 */
    int pred_reg;              /* PRED field [11:8] in bundle header (0 = unconditional) */
} bundle_entry;

/* Rebuild the bundle plan for one section (called each resolve pass). */
void saffron_plan_bundles(section *sec);

/* Look up the bundle_entry for a head instruction (NULL if not a head). */
bundle_entry *saffron_find_bundle(instruction *ip);

/* Return 1 if 'ip' is a bundle member (not a head) — size should be 0. */
int saffron_is_member(instruction *ip);

/* Encode a fully-packed 32-byte bundle for head + its members. */
dblock *saffron_encode_bundle(bundle_entry *be, section *sec, taddr pc);

#endif /* SAFFRON_BUNDLE_H */
