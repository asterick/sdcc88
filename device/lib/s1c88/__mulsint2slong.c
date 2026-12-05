/*-------------------------------------------------------------------------
   __mulsint2slong.c - routine for signed 16x16 -> 32 bit multiplication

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

/* Modulo 2^32 the signed product equals the unsigned product of the operand
   bit patterns, minus (b << 16) if a is negative and (a << 16) if b is
   negative. */

#include <sdcc-lib.h>

extern unsigned long _uwmul16 (unsigned int a, unsigned int b) __SDCC_NONBANKED;

long
_swmul16 (int a, int b) __SDCC_NONBANKED
{
    unsigned long u = _uwmul16 ((unsigned int)a, (unsigned int)b);

    if (a < 0)
        u -= (unsigned long)(unsigned int)b << 16;
    if (b < 0)
        u -= (unsigned long)(unsigned int)a << 16;

    return (long)u;
}

/* Define the support routine symbol ___mulsint2slong as an alias of _swmul16. */
void
_swmul16_alias (void) __naked
{
    __asm
        .globl ___mulsint2slong
        ___mulsint2slong = __swmul16
    __endasm;
}
