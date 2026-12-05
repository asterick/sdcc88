/* lks1c88.c */

/*
 *  Copyright (C) 2026  Bryon Vandiver
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "aslink.h"
#include "lks1c88.h"

/*)Module       lks1c88.c
 *
 *      The module lks1c88.c contains the S1C88 specific parts of
 *      relocation: resolving and relaxing banked branches.
 *
 *      The assembler emits a branch to a target outside its own
 *      module as a six byte banked branch
 *
 *              CE C4 bank      ld nb,#bank
 *              op lo hi        <branch> disp16
 *
 *      whose bank byte carries an R_S1C88_BANK relocation.  The
 *      linker stores the bank of the target there.  When the target
 *      is in the common bank or in the bank of the branch itself
 *      the bank switch is not needed:
 *
 *        - in a relocatable area the `ld nb` is removed and all
 *          code laid out behind it moves down by three bytes;
 *
 *        - in an absolute area, where addresses are fixed, the
 *          branch is moved to the front of its six bytes and
 *          the rest is filled with NOPs.
 *
 *      Which `ld nb` instructions are removed is decided by
 *      s1c88_plan(), which relocates all input once without
 *      producing output; the functions called from relr3() then
 *      apply the plan while the output is written.
 *
 *      lks1c88.c contains the following functions:
 *              void    s1c88_plan()
 *              a_uint  s1c88_addr()
 *              a_uint  s1c88_record()
 *              a_uint  s1c88_symbol()
 *              a_uint  s1c88_area()
 *              void    s1c88_bank()
 *              void    s1c88_branch()
 */

#define OP_NOP          0xFF
#define LD_NB_SIZE      3

/*
 * A branch is only relaxed when its target is this far inside the
 * reach of a 16-bit displacement, so that the decision still holds
 * after other code has moved.
 */
#define REACH_MARGIN    256

int     s1c88_planning;

/*
 * Address of the bank byte of every `ld nb` that is removed,
 * in ascending order once the plan is complete.
 */
static  a_uint  *removed;
static  int     nremoved, maxremoved;

/*
 * Decision for every banked branch, in the order relr3() sees them.
 * The order is the same while planning and while writing output.
 */
static  char    *slot_removed;
static  int     nslots, maxslots;
static  int     slot;

/*
 * Relocatable areas in address order.  Areas the linker placed
 * back to back form a chain; removing bytes moves the rest of
 * the chain only.
 */
struct  span {
        a_uint  base;
        a_uint  end;
        a_uint  chain;
};
static  struct  span    *spans;
static  int     nspans;

/*
 * Set when the branch of the banked branch being relocated
 * is to be moved to the front of its slot.
 */
static  int     move_branch;

static int
cmp_addr(const void *a, const void *b)
{
        a_uint x = *(const a_uint *) a, y = *(const a_uint *) b;
        return (x < y) ? -1 : (x > y) ? 1 : 0;
}

static int
cmp_span(const void *a, const void *b)
{
        const struct span *x = (const struct span *) a;
        const struct span *y = (const struct span *) b;
        return (x->base < y->base) ? -1 : (x->base > y->base) ? 1 : 0;
}

/*
 * Number of removed `ld nb` instructions below addr.
 */
static int
removed_below(a_uint addr)
{
        int lo = 0, hi = nremoved;

        while (lo < hi) {
                int mid = (lo + hi) / 2;
                if (removed[mid] < addr)
                        lo = mid + 1;
                else
                        hi = mid;
        }
        return lo;
}

/*
 * Build the chains of relocatable areas.  A chain ends at an area
 * with an explicit base address, at a gap in the layout and at a
 * 64K boundary.
 */
static void
build_chains(void)
{
        struct area *p;
        int n = 0, i;

        for (p = areap; p; p = p->a_ap)
                n++;
        free(spans);
        spans = (struct span *) calloc(n ? n : 1, sizeof(struct span));
        nspans = 0;
        if (spans == NULL)
                return;
        for (p = areap; p; p = p->a_ap) {
                if ((p->a_flag & A3_ABS) || p->a_size == 0)
                        continue;
                spans[nspans].base  = p->a_addr;
                spans[nspans].end   = p->a_addr + p->a_size;
                spans[nspans].chain = p->a_bset ? 1 : 0;
                nspans++;
        }
        if (nspans > 1)
                qsort(spans, nspans, sizeof(struct span), cmp_span);
        for (i = 0; i < nspans; i++) {
                int based = (int) spans[i].chain;
                if (i == 0 || based
                    || spans[i].base != spans[i-1].end
                    || (spans[i].base & ~(a_uint) 0xFFFF) != (spans[i-1].base & ~(a_uint) 0xFFFF))
                        spans[i].chain = spans[i].base;
                else
                        spans[i].chain = spans[i-1].chain;
        }
}

/*
 * Start of the chain holding addr; addr itself when it is in no
 * relocatable area.  The address just past an area belongs to it.
 */
static a_uint
chain_start(a_uint addr)
{
        int i;

        for (i = 0; i < nspans; i++)
                if (spans[i].base <= addr && addr <= spans[i].end)
                        return spans[i].chain;
        return addr;
}

/*
 * Number of bytes addr moves down.
 */
static a_uint
shift(a_uint addr)
{
        a_uint chain = chain_start(addr);

        if (chain >= addr)
                return 0;
        return (a_uint) (LD_NB_SIZE * (removed_below(addr) - removed_below(chain)));
}

/*
 * True while output is written and code has moved.
 */
static int
relocating(void)
{
        return !s1c88_planning && nremoved > 0;
}

/*
 * True when the banked branch whose bank byte is at rtval[rtp] follows
 * the conditional hop `jrs cc,+7` the assembler emits for branch
 * conditions without a long form.  The hop skips the whole six bytes,
 * so they must stay in place.
 */
static int
after_hop(int rtp, int rtofst)
{
        return rtp - 5 >= rtofst
            && rtval[rtp - 5] == 0xCE
            && (rtval[rtp - 4] & 0xF8) == 0xE0
            && rtval[rtp - 3] == 0x07;
}

/*
 * Decide whether the `ld nb` of a banked branch in a relocatable area
 * can be removed, and record its address if so.
 *
 *      target          address of the branch target
 *      here            address of the bank byte
 */
static int
plan_removal(a_uint target, a_uint here, int tbank, int cbank, int rtp, int rtofst)
{
        long disp;

        if (!(tbank == 0 || tbank == cbank))
                return 0;
        /* the whole `ld nb` must be in this T line */
        if (rtp - 2 < rtofst)
                return 0;
        if (after_hop(rtp, rtofst))
                return 0;
        disp = (long) target - ((long) here - 2 + 3);
        if (disp < -(32768 - REACH_MARGIN) || disp > (32767 - REACH_MARGIN))
                return 0;
        if (nremoved == maxremoved) {
                maxremoved = maxremoved ? maxremoved * 2 : 64;
                removed = (a_uint *) realloc(removed, maxremoved * sizeof(a_uint));
                if (removed == NULL) {
                        maxremoved = nremoved = 0;
                        return 0;
                }
        }
        removed[nremoved++] = here;
        return 1;
}

static void
record_slot(int v)
{
        if (nslots >= maxslots) {
                maxslots = maxslots ? maxslots * 2 : 128;
                slot_removed = (char *) realloc(slot_removed, maxslots);
                if (slot_removed == NULL) {
                        maxslots = 0;
                        return;
                }
        }
        slot_removed[nslots++] = (char) v;
}

/*)Function     void    s1c88_plan()
 *
 *      The function s1c88_plan() decides which banked branches are
 *      relaxed.  It is called once all areas have their addresses and
 *      before any output is produced.  All input files and library
 *      modules are relocated with the output files still closed, so
 *      that s1c88_bank() sees every banked branch and its target.
 *
 *      local variables:
 *              saved copies of the input scanning state
 *
 *      global variables:
 *              the input scanning state of lkmain.c
 *              int     s1c88_planning  set during the call
 *
 *      functions called:
 *              int     nxtline()       lklex.c
 *              void    link()          lkmain.c
 *              void    library()       lklibr.c
 *              void    reloc()         lkrloc.c
 *
 *      side effects:
 *              The plan is recorded for the following output pass.
 */

void
s1c88_plan(void)
{
        struct lfile *save_cfp = cfp, *save_filep = filep;
        FILE *save_sfp = sfp;
        struct head *save_hp = hp;
        int save_pass = pass, save_radix = radix, save_uflag = uflag;
        a_uint save_p_mask = p_mask;

        s1c88_planning = 1;
        nslots = 0;
        pass = 1;
        uflag = 0;
        cfp = NULL;
        sfp = NULL;
        filep = linkp->f_flp;
        hp = NULL;
        p_mask = DEFAULT_PMASK;
        radix = 10;
        while (nxtline()) {
                ip = ib;
                link();
        }
        library();
        reloc('E');
        s1c88_planning = 0;

        cfp = save_cfp;
        sfp = save_sfp;
        filep = save_filep;
        hp = save_hp;
        pass = save_pass;
        radix = save_radix;
        uflag = save_uflag;
        p_mask = save_p_mask;

        if (nremoved > 1)
                qsort(removed, nremoved, sizeof(a_uint), cmp_addr);
        build_chains();
        slot = 0;
}

/*)Function     a_uint  s1c88_addr(addr)
 *
 *              a_uint  addr            address as laid out by lnkarea()
 *
 *      The function s1c88_addr() returns the address addr has in the
 *      output, after relaxed branches have moved code down.  The area
 *      and symbol tables keep the addresses lnkarea() assigned.
 */

a_uint
s1c88_addr(a_uint addr)
{
        return addr - shift(addr);
}

/*)Function     a_uint  s1c88_record(base)
 *
 *              a_uint  base            load address of the T line
 *
 *      The function s1c88_record() is called at the start of relr3()
 *      for each T line.  It moves the load address stored in the
 *      T line to its place in the output and returns it.
 */

a_uint
s1c88_record(a_uint base)
{
        a_uint d;

        move_branch = 0;
        if (relocating() && ap != NULL && !(ap->a_flag & A3_ABS)) {
                d = shift(base);
                if (d)
                        base = adb_xb((a_uint) (0 - d), 0);
        }
        return base;
}

/*)Function     a_uint  s1c88_symbol(target)
 *
 *              a_uint  target          value of a referenced symbol
 *
 *      The function s1c88_symbol() returns the value of the symbol in
 *      the output.
 */

a_uint
s1c88_symbol(a_uint target)
{
        if (relocating())
                target -= shift(target);
        return target;
}

/*)Function     a_uint  s1c88_area(base, mode, rtp)
 *
 *              a_uint  base            address of a referenced area
 *              int     mode            relocation mode
 *              int     rtp             index of the relocated field
 *
 *      The function s1c88_area() returns the area address to relocate
 *      the field at rtval[rtp] with.  The field holds an offset into
 *      the area; the address is corrected by the distance the code at
 *      that offset has moved.
 */

a_uint
s1c88_area(a_uint base, int mode, int rtp)
{
        a_uint offset;

        if (!relocating())
                return base;
        if (!(mode & R3_BYTE))
                offset = rtval[rtp] | (rtval[rtp + 1] << 8);
        else if (mode & R_BYT3)
                offset = rtval[rtp] | (rtval[rtp + 1] << 8) | (rtval[rtp + 2] << 16);
        else
                offset = 0;
        return base - shift((base + offset) & a_mask);
}

/*)Function     void    s1c88_bank(target, rtp, rtofst)
 *
 *              a_uint  target          address of the branch target
 *              int     rtp             index of the bank byte
 *              a_uint *rtofst          T line index to offset adjustment
 *
 *      The function s1c88_bank() relocates the bank byte of a banked
 *      branch.  While planning it records whether the `ld nb` can be
 *      removed.  While writing output it removes the `ld nb`, moves
 *      the branch in front of it, replaces it by NOPs, or stores the
 *      bank of the target.
 */

void
s1c88_bank(a_uint target, int rtp, a_uint *rtofst)
{
        a_uint here = pc + (rtp - *rtofst);
        int tbank = (int) ((target >> 16) & 0xFF);
        int cbank = (int) ((here >> 16) & 0xFF);
        int fixed = (ap != NULL) && (ap->a_flag & A3_ABS);
        int same = (tbank == 0 || tbank == cbank);
        /* the `ld nb` may have ended the previous T line */
        int whole = rtp - 2 >= (int) *rtofst;
        int k;

        if (s1c88_planning) {
                record_slot(fixed ? 0 : plan_removal(target, here, tbank, cbank, rtp, (int) *rtofst));
                return;
        }

        k = slot++;
        if (slot_removed != NULL && k < nslots && slot_removed[k]) {
                rtflg[rtp - 2] = 0;
                rtflg[rtp - 1] = 0;
                rtflg[rtp] = 0;
                *rtofst += LD_NB_SIZE;
                return;
        }

        /* s1c88_branch() moves the branch once its displacement is known */
        if (fixed && same && whole && rtp + 3 < rtcnt && !after_hop(rtp, (int) *rtofst)) {
                move_branch = 1;
                return;
        }

        if (same && whole) {
                rtval[rtp - 2] = OP_NOP;
                rtval[rtp - 1] = OP_NOP;
                rtval[rtp] = OP_NOP;
        } else {
                rtval[rtp] = tbank;
        }
}

/*)Function     void    s1c88_branch(mode, rtp, relv)
 *
 *              int     mode            relocation mode
 *              int     rtp             index of the relocated field
 *              a_uint  relv            relocated value
 *
 *      The function s1c88_branch() is called for each relocated field.
 *      If the field is the displacement of a banked branch that
 *      s1c88_bank() chose to move, the branch is moved to the front of
 *      its slot and the three bytes behind it are filled with NOPs.
 */

void
s1c88_branch(int mode, int rtp, a_uint relv)
{
        a_uint disp;

        if (!move_branch || !(mode & R3_PCR) || (mode & R3_BYTE))
                return;
        disp = relv + LD_NB_SIZE;
        rtval[rtp - 4] = rtval[rtp - 1];
        rtval[rtp - 3] = (int) (disp & 0xFF);
        rtval[rtp - 2] = (int) ((disp >> 8) & 0xFF);
        rtval[rtp - 1] = OP_NOP;
        rtval[rtp] = OP_NOP;
        rtval[rtp + 1] = OP_NOP;
        move_branch = 0;
}
