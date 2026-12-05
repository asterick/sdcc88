/* lks1c88.h */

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

#ifndef __LKS1C88_H
#define __LKS1C88_H

/*
 * Relocation mode of the bank byte of an S1C88 banked branch
 *
 *      ld nb,#bank ; <branch> disp16
 *
 * The linker stores the bank of the branch target in it.
 */
#define R_S1C88_BANK    0x800

extern  int     s1c88_planning; /*      set while s1c88_plan() rereads
                                 *      the input files
                                 */

extern  void            s1c88_plan(void);
extern  a_uint          s1c88_addr(a_uint addr);
extern  a_uint          s1c88_record(a_uint base);
extern  a_uint          s1c88_symbol(a_uint target);
extern  a_uint          s1c88_area(a_uint base, int mode, int rtp);
extern  void            s1c88_bank(a_uint target, int rtp, a_uint *rtofst);
extern  void            s1c88_branch(int mode, int rtp, a_uint relv);

#endif  /* __LKS1C88_H */
