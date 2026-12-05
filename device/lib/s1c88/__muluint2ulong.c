/*-------------------------------------------------------------------------
   __muluint2ulong.c - routine for unsigned 16x16 -> 32 bit multiplication

   Copyright (C) 2026, Bryon Vandiver

   This library is free software; you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by the
   Free Software Foundation; either version 2, or (at your option) any
   later version.

   This library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this library; see the file COPYING. If not, write to the
   Free Software Foundation, 51 Franklin Street, Fifth Floor, Boston,
   MA 02110-1301, USA.

   As a special exception, if you link this library with other files,
   some of which are compiled with SDCC, to produce an executable,
   this library does not by itself cause the resulting executable to
   be covered by the GNU General Public License. This exception does
   not however invalidate any other reasons why the executable file
   might be covered by the GNU General Public License.
-------------------------------------------------------------------------*/

/* The product is the sum of four 8x8 -> 16 bit partial products, each a
   single MLT instruction.  The partial products must have 16-bit type: a
   multiplication with a 32-bit result would be compiled into a call to this
   routine. */

#include <sdcc-lib.h>

unsigned long
_uwmul16 (unsigned int a, unsigned int b) __SDCC_NONBANKED
{
    unsigned char ah = a >> 8, bh = b >> 8;

    unsigned int ll = (unsigned char)a * (unsigned char)b;    /* bytes 0..1 */
    unsigned int lh = (unsigned char)a * bh;                  /* bytes 1..2 */
    unsigned int hl = ah * (unsigned char)b;                  /* bytes 1..2 */
    unsigned int hh = ah * bh;                                /* bytes 2..3 */

    unsigned long mid = (unsigned long)lh + hl;               /* up to 17 bits */
    return (unsigned long)ll + (mid << 8) + ((unsigned long)hh << 16);
}

/* Define the support routine symbol ___muluint2ulong as an alias of _uwmul16;
   a C identifier cannot produce that name. */
void
_uwmul16_alias (void) __naked
{
    __asm
        .globl ___muluint2ulong
        ___muluint2ulong = __uwmul16
    __endasm;
}
