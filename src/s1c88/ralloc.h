/*-------------------------------------------------------------------------

  ralloc.h - register allocation for the Epson S1C88

                Written By -  Sandeep Dutta . sandeep.dutta@usa.net (1998)

   This program is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2, or (at your option) any
   later version.
   
   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.
   
   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
   
   In other words, you are welcome to use, share and improve this program.
   You are forbidden to forbid anyone else to use, share and improve
   what you give them.   Help stamp out software-hoarding!  
-------------------------------------------------------------------------*/
#include "SDCCicode.h"
#include "SDCCBBlock.h"
#ifndef S1C88_RALLOC_H
#define S1C88_RALLOC_H 1

enum
{
  /* The byte registers the allocator assigns: A, B, L, H.  IYL and IYH
     only name the two bytes of IY inside asmops; IY is not byte addressable
     and they are never allocated. */
  A_IDX = 0,
  B_IDX,
  L_IDX,
  H_IDX,
  IY_BYTE0_IDX,
  IY_BYTE1_IDX,
  CND_IDX,

  // These pairs are for internal use in code generation only.
  IY_IDX,
  HL_IDX
};

enum
{
  REG_GPR = 2,
  REG_CND = 4
};

/* definition for the registers */
typedef struct reg_info
{
  short type;                   /* can have value 
                                   REG_GPR or REG_CND */
  short rIdx;                   /* index into register table */
  char *name;                   /* name */
  unsigned isFree:1;            /* is currently unassigned  */
} reg_info;

extern reg_info *regsS1C88;

reg_info *s1c88_regWithIdx (int);

void s1c88_assignRegisters (ebbIndex *);
bitVect *s1c88_rUmaskForOp (const operand * op);

void s1c88SpillThis (symbol *);
iCode *s1c88_ralloc2_cc(ebbIndex *ebbi);

void S1C88RegFix (eBBlock ** ebbs, int count);
#endif
